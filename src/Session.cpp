#include "Session.h"
#include "window/WindowManager.h"
#include <fstream>
#include <sstream>

Session::Session(AgentConfig agent, bool cpu, std::string routing) {
    std::ifstream file("config/config.json");
    auto config = nlohmann::json::parse(file);
    LlmConfig cfg;
    config.at("model_path").get_to(cfg.model_path);
    cfg.n_ctx = config.value("n_ctx", cfg.n_ctx);
    cfg.n_gpu_layers = cpu ? 0 : config.value("n_gpu_layers", cfg.n_gpu_layers);
    cfg.temperature = config.value("temperature", cfg.temperature);
    cfg.max_tokens = config.value("max_tokens", cfg.max_tokens);
    agent.max_steps = config.value("max_steps", agent.max_steps);
    std::ifstream promptFile("config/prompt.txt");
    std::ostringstream system;
    system << promptFile.rdbuf();
    if (system.str().empty()) throw std::runtime_error("Missing or empty config/prompt.txt");

    tools.load_registered();
    if (routing.empty()) routing = config.value("router", "main");
    if (routing != "main" && routing != "small")
        throw std::runtime_error("Expected --router main or small");
    engine = std::make_unique<LlmEngine>(cfg);
    if (routing == "small") {
        LlmConfig local;
        local.model_path = config.at("router_model_path").get<std::string>();
        local.n_gpu_layers = 0;
        local.n_ctx = 2048;
        local.n_threads = config.value("router_threads", 6);
        local.max_tokens = 32;
        small = std::make_unique<LlmEngine>(local);
    }
    voice = VoiceInput{config.value("whisper_cli", ""), config.value("whisper_model", ""),
                     config.value("voice_seconds", 6), cpu || config.value("whisper_cpu", false)};
    prompt = system.str();
    routeLabel = routing + (small || !cfg.n_gpu_layers ? " CPU" : " GPU");
    router = std::make_unique<IntentRouter>(small ? *small : *engine, tools);
    loop = std::make_unique<AgentLoop>(*engine, tools, *router, agent);
}

std::string Session::windows(const std::string& filter) const {
    auto items = WindowManager::list(filter);
    if (items.empty()) return "Окна не найдены.";
    std::ostringstream out;
    for (const auto& w : items)
        out << WindowManager::label(w) << (w.minimized ? " [свёрнуто]" : "")
            << (w.edit ? " [доступен ввод]" : "") << '\n';
    return out.str();
}
