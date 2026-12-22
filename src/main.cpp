#include "voice/VoiceInput.h"
#include <chrono>
#include <memory>
#include "tools/AppCatalog.h"
#include "window/WindowManager.h"
#include "ConsoleInput.h"
#include <windows.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include "agent/AgentLoop.h"

int main(int argc, char** argv) try {
    SetConsoleOutputCP(CP_UTF8);
    AgentConfig agent;
    bool cpu = false, timing = false;
    std::string routing;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--dry-run") agent.dry_run = true;
        else if (arg == "--cpu") cpu = true;
        else if (arg == "--route-timing") timing = true;
        else if (arg == "--router" && i + 1 < argc) routing = argv[++i];
        else throw std::runtime_error("Usage: ai_assistant [--dry-run] [--cpu] [--router main|small] [--route-timing]");
    }
    std::ifstream file("config/config.json");
    auto config = nlohmann::json::parse(file);
    LlmConfig cfg;
    config.at("model_path").get_to(cfg.model_path);
    cfg.n_ctx = config.value("n_ctx", cfg.n_ctx);
    cfg.n_gpu_layers = cpu ? 0 : config.value("n_gpu_layers", cfg.n_gpu_layers);
    cfg.temperature = config.value("temperature", cfg.temperature);
    cfg.max_tokens = config.value("max_tokens", cfg.max_tokens);
    agent.max_steps = config.value("max_steps", agent.max_steps);
    std::ifstream prompt("config/prompt.txt");
    std::ostringstream system;
    system << prompt.rdbuf();
    if (system.str().empty()) throw std::runtime_error("Missing or empty config/prompt.txt");

    ToolRegistry tools;
    tools.load_registered();
    if (routing.empty()) routing = config.value("router", "main");
    if (routing != "main" && routing != "small")
        throw std::runtime_error("Expected --router main or small");
    LlmEngine engine(cfg);
    std::unique_ptr<LlmEngine> small;
    if (routing == "small") {
        LlmConfig local;
        local.model_path = config.at("router_model_path").get<std::string>();
        local.n_gpu_layers = 0;
        local.n_ctx = 2048;
        local.n_threads = config.value("router_threads", 6);
        local.max_tokens = 32;
        small = std::make_unique<LlmEngine>(local);
    }
    std::cout << "[router] " << routing << (small || !cfg.n_gpu_layers ? " CPU" : " GPU") << std::endl;
    IntentRouter router(small ? *small : engine, tools);
    AgentLoop loop(engine, tools, router, agent);
    std::cout << (agent.dry_run ? "[dry-run] Действия моделируются." : "/apps — список программ. Прямой запуск по точному имени без подтверждения.") << std::endl;
    VoiceInput voice{config.value("whisper_cli", ""), config.value("whisper_model", ""),
                     config.value("voice_seconds", 6), cpu || config.value("whisper_cpu", false)};
    std::cout << "/voice — голосовая команда, /tools — инструменты, /exit — выход.\n";
    std::string input;
    while (std::cout << "> " << std::flush && readLineUtf8(input)) {
        if (input == "/exit" || input == "\\exit") break;
        if (input == "/windows" || input.starts_with("/windows ")) {
            auto windows = WindowManager::list(input.size() > 8 ? input.substr(9) : "");
            if (windows.empty()) std::cout << "Окна не найдены.\n";
            for (const auto& w : windows)
                std::cout << WindowManager::label(w) << (w.minimized ? " [свёрнуто]" : "")
                          << (w.edit ? " [доступен ввод]" : "") << '\n';
            continue;
        }
        if (input == "/apps" || input.starts_with("/apps ")) {
            std::cout << AppCatalog::list(input.size() > 5 ? input.substr(6) : "") << std::endl;
            continue;
        }
        if (input == "/type") { std::cout << "Использование: /type текст\n"; continue; }
        if (input == "/tools") { std::cout << tools.describe_all(); continue; }
        if (input == "/reset") { loop.reset(); continue; }
        if (input.empty()) continue;
        try {
            if (input == "/route" || input.starts_with("/route ")) {
                if (input.size() <= 7) std::cout << "Использование: /route запрос\n";
                else {
                    const auto start = std::chrono::steady_clock::now();
                    const auto intent = router.route(input.substr(7));
                    const auto elapsed = std::chrono::steady_clock::now() - start;
                    std::cout << intent.describe();
                    if (timing) std::cout << " " << std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count() << "us";
                    std::cout << std::endl;
                }
                continue;
            }
            if (input == "/voice" || input.starts_with("/voice ")) {
                auto path = input.size() > 7 ? input.substr(7) : "";
                if (path.size() >= 2 && path.front() == '"' && path.back() == '"')
                    path = path.substr(1, path.size()-2);
                input = voice.transcribe(path);
                std::cout << "Распознано: " << input << std::endl;
                if (!agent.dry_run) {
                    std::cout << "Отправить ассистенту? [y/N] " << std::flush;
                    std::string answer;
                    if (!readLineUtf8(answer) || answer != "y") continue;
                }
            }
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
