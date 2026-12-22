#include "agent/ToolRegistry.h"
#include <cassert>
#include <stdexcept>

class SampleTool final : public Tool {
public:
    std::string name() const override { return "sample"; }
    std::string description() const override { return "Test only"; }
    std::string args_schema() const override {
        return R"({"type":"object","properties":{"n":{"type":"integer"},"flag":{"type":"boolean"},"level":{"type":"string","enum":["a","b"]}},"required":["n"]})";
    }
    ToolResult invoke(const nlohmann::json&) override { return {true, "executed"}; }
};
REGISTER_TOOL(SampleTool)

int main() {
    ToolRegistry registry;
    registry.load_registered();
    assert(registry.routing_grammar().find("\"sample\"") != std::string::npos);
    const auto grammar = registry.args_grammar("sample");
    assert(grammar.find("flag") != std::string::npos);
    assert(registry.valid("sample", {{"n", 3}}));
    assert(registry.valid("sample", {{"n", 1}, {"flag", true}, {"level", "b"}}));
    assert(!registry.valid("sample", {{"n", 3.5}}));
    assert(!registry.valid("sample", {{"n", 1}, {"level", "c"}}));
    assert(!registry.valid("sample", {{"flag", true}}));
    assert(!registry.valid("sample", {{"n", 1}, {"extra", 2}}));
    assert(!registry.valid("unknown", {{"n", 1}}));
    auto* tool = registry.find("sample");
    assert(tool->execute({{"n", 1}}, {true, false, ""}).output != "executed");
    try { registry.load_registered(); return 1; }
    catch (const std::invalid_argument&) {}
}
