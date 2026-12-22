#include "Session.h"
#include <chrono>
#include "tools/AppCatalog.h"
#include "ConsoleInput.h"
#include <windows.h>
#include <iostream>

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
    Session session(agent, cpu, routing);
    auto& loop = *session.loop;
    auto& router = *session.router;
    auto& tools = session.tools;
    auto& voice = session.voice;
    std::cout << "[router] " << session.routeLabel << std::endl;
    std::cout << (agent.dry_run ? "[dry-run] Действия моделируются." : "/apps — список программ. Прямой запуск по точному имени без подтверждения.") << std::endl;
    std::cout << "/voice — голосовая команда, /tools — инструменты, /exit — выход.\n";
    std::string input;
    while (std::cout << "> " << std::flush && readLineUtf8(input)) {
        if (input == "/exit" || input == "\\exit") break;
        if (input == "/windows" || input.starts_with("/windows ")) {
            std::cout << session.windows(input.size() > 8 ? input.substr(9) : "") << std::endl;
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
            std::cout << loop.run(input, session.prompt) << std::endl;
        } catch (const std::exception& e) {
            std::cerr << e.what() << std::endl;
        }
    }
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
