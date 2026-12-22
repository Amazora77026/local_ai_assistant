#include "agent/ToolRegistry.h"
#include <ctime>

class GetTimeTool final : public Tool {
public:
    std::string name() const override { return "get_time"; }
    std::string description() const override { return "Узнать текущее местное время, сколько сейчас времени."; }
    std::string args_schema() const override {
        return R"({"type":"object","properties":{}})";
    }
    ToolResult invoke(const nlohmann::json&) override {
        auto now = std::time(nullptr);
        std::tm local{};
        char buf[16]{};
        if (localtime_s(&local, &now) || !std::strftime(buf, sizeof(buf), "%H:%M:%S", &local))
            return {false, "Время недоступно."};
        return {true, buf};
    }
};

REGISTER_TOOL(GetTimeTool)
