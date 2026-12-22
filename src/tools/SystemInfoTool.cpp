#include "agent/ToolRegistry.h"
#include <windows.h>
#include <iomanip>
#include <sstream>

namespace {
std::string capacity(ULONGLONG freeBytes, ULONGLONG totalBytes) {
    constexpr double gib = 1024.0 * 1024 * 1024;
    std::ostringstream text;
    text << std::fixed << std::setprecision(1) << freeBytes / gib << " из " << totalBytes / gib << " ГиБ";
    return text.str();
}
class InfoTool : public Tool {
public:
    std::string args_schema() const override { return R"({"type":"object","properties":{}})"; }
};

class MemoryTool final : public InfoTool {
public:
    std::string name() const override { return "get_ram"; }
    std::string description() const override { return "Свободная и общая оперативная память компьютера (ОЗУ)."; }
    ToolResult invoke(const nlohmann::json&) override {
        MEMORYSTATUSEX stats{};
        stats.dwLength = sizeof(stats);
        if (!GlobalMemoryStatusEx(&stats)) return {false, "Не удалось получить данные ОЗУ."};
        return {true, "Свободно ОЗУ: " + capacity(stats.ullAvailPhys, stats.ullTotalPhys)};
    }
};

class DiskTool final : public InfoTool {
public:
    std::string name() const override { return "get_disk_space"; }
    std::string description() const override { return "Свободное место на локальных дисках компьютера."; }
    ToolResult invoke(const nlohmann::json&) override {
        std::string out;
        DWORD drives = GetLogicalDrives();
        for (int i = 0; i < 26; ++i) {
            if (!(drives & (1u << i))) continue;
            char root[] = "A:\\";
            root[0] += static_cast<char>(i);
            if (GetDriveTypeA(root) != DRIVE_FIXED) continue;
            ULARGE_INTEGER available{}, total{};
            if (GetDiskFreeSpaceExA(root, &available, &total, nullptr))
                out += std::string(root, 2) + " свободно " + capacity(available.QuadPart, total.QuadPart) + "\n";
        }
        if (out.empty()) return {false, "Нет доступных локальных дисков."};
        out.pop_back();
        return {true, out};
    }
};

class DateTool final : public InfoTool {
public:
    std::string name() const override { return "get_date"; }
    std::string description() const override { return "Какая сегодня дата, число и день недели."; }
    ToolResult invoke(const nlohmann::json&) override {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        const char* days[] = {"воскресенье","понедельник","вторник","среда","четверг","пятница","суббота"};
        std::ostringstream text;
        text << days[now.wDayOfWeek] << ", " << std::setfill('0') << std::setw(2) << now.wDay
             << "." << std::setw(2) << now.wMonth << "." << now.wYear;
        return {true, text.str()};
    }
};
}

REGISTER_TOOL(MemoryTool)
REGISTER_TOOL(DiskTool)
REGISTER_TOOL(DateTool)
