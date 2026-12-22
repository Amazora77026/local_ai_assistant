#include "ConsoleInput.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include "agent/AgentLoop.h"
#include "tools/OpenAppTool.h"
#include "tools/TypeTextTool.h"
#include "tools/FinishTool.h"

int main(int argc, char** argv) try {
    SetConsoleOutputCP(CP_UTF8);
    AgentConfig agent;
    agent.dry_run = argc == 2 && std::string(argv[1]) == "--dry-run";
    if (argc > 1 && !agent.dry_run) throw std::runtime_error("Usage: ai_assistant [--dry-run]");
    std::ifstream file("config/config.json");
    auto config = nlohmann::json::parse(file);
    LlmConfig cfg;
    config.at("model_path").get_to(cfg.model_path);
    cfg.n_ctx = config.value("n_ctx", cfg.n_ctx);
    cfg.n_gpu_layers = config.value("n_gpu_layers", cfg.n_gpu_layers);
    cfg.temperature = config.value("temperature", cfg.temperature);
    cfg.max_tokens = config.value("max_tokens", cfg.max_tokens);
    agent.max_steps = config.value("max_steps", agent.max_steps);
    std::ifstream prompt("config/prompt.txt");
    std::ostringstream system;
    system << prompt.rdbuf();
    if (system.str().empty()) throw std::runtime_error("Missing or empty config/prompt.txt");

    ToolRegistry tools;
    tools.register_tool(std::make_unique<OpenAppTool>());
    tools.register_tool(std::make_unique<TypeTextTool>());
    tools.register_tool(std::make_unique<FinishTool>());
    LlmEngine engine(cfg);
    AgentLoop loop(engine, tools, agent);
    std::cout << (agent.dry_run ? "[dry-run] Действия моделируются." : "Подтверждение действий: y") << std::endl;
    std::string input;
    while (std::cout << "> " << std::flush && readLineUtf8(input)) {
        if (input == "/exit") break;
        if (input == "/reset") { loop.reset(); continue; }
        if (input.empty()) continue;
        try {
            std::cout << loop.run(input, system.str()) << std::endl;
        } catch (const std::exception& e) {
            std::cerr << e.what() << std::endl;
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
