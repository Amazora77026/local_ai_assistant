#include <cstdio>
#include <exception>
#include <fstream>
#include <string>
#include <vector>
#include <sqlite3.h>
#include <windows.h>
#include <nlohmann/json.hpp>
#include "llm/LlmEngine.h"
#include "agent/ToolRegistry.h"
#include "agent/AgentLoop.h"
#include "agent/grammar.h"
#include "tools/OpenAppTool.h"
#include "tools/TypeTextTool.h"
#include "tools/FinishTool.h"

int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    std::printf("========================================\n");
    std::printf("  AI Assistant - skeleton check\n");
    std::printf("========================================\n");

    std::printf("[check] sqlite3: %s\n", sqlite3_libversion());

    // --- 1. Читаем config.json ПЕРВЫМ ---
    std::string model_path = "models/Qwen2.5-7B-Instruct-Q4_K_M.gguf";

    try {
        std::ifstream f("config/config.json");
        if (f) {
            nlohmann::json j = nlohmann::json::parse(f);
            model_path = j.value("model_path", model_path);
            std::printf("[check] config.json: model=%s\n", model_path.c_str());
        }
        else {
            std::printf("[warn] config/config.json not found, using default\n");
        }
    }
    catch (const std::exception& e) {
        std::printf("[warn] config.json: %s\n", e.what());
    }

    LlmConfig lcfg;
    lcfg.model_path = model_path;

    // --- 2. Всё, что может бросить ---
    try {
        LlmEngine engine(lcfg);
        std::printf("[check] LlmEngine: backend initialized (model=%s)\n",
            lcfg.model_path.c_str());

        ToolRegistry tools;
        std::printf("[check] ToolRegistry: %zu tools\n", tools.names().size());

        AgentConfig acfg;
        AgentLoop loop(engine, tools, acfg);
        std::printf("[check] AgentLoop: constructed, stop requested\n");

        // --- TEMP: тест 1 — обычный chat ---
        {
            std::vector<Message> msgs = {
                { "system", "You are a helpful assistant. Reply in 3 words." },
                { "user", "Say hello." }
            };
            std::string resp = engine.chat(msgs);
            std::printf("\n[test1] chat() response: '%s'\n\n", resp.c_str());
        }

        // --- TEMP: тест 2 — chat_grammar() с GBNF tool-call ---
        {
            std::vector<Message> msgs = {
                { "system",
                 "You are a computer-control assistant. "
                 "Reply with a single JSON tool-call, no explanations." },
                { "user",
                 "Call the tool 'finish' with args {\"text\": \"привет\"}." }
            };

            std::string resp = engine.chat_grammar(msgs, TOOL_CALL_GRAMMAR);
            std::printf("\n[test2] chat_grammar() raw: '%s'\n", resp.c_str());

            // Проверяем, что грамматика сработала — ответ должен быть валидным JSON
            try {
                nlohmann::json j = nlohmann::json::parse(resp);
                std::string tool = j.value("tool", std::string("?"));
                std::printf("[test2] JSON valid! tool='%s'\n", tool.c_str());
            }
            catch (const std::exception& e) {
                std::printf("[test2] JSON parse failed: %s\n", e.what());
            }
            std::printf("\n");
        }
        OpenAppTool open_tool;
        auto r = open_tool.invoke(nlohmann::json{{"name", "notepad"}});
        std::printf("open_app: ok=%d '%s'\n", (int)r.ok, r.output.c_str());
        Sleep(1000);

        TypeTextTool type_tool;
        auto r1 = type_tool.invoke(nlohmann::json{ { "text", "привет, это type_text!" } });
        std::printf("[test4] type_text: ok=%d '%s'\n", (int)r1.ok, r1.output.c_str());

        FinishTool finish_tool;
        auto r2 = finish_tool.invoke(nlohmann::json{ { "text", "готово" } });
        std::printf("[test5] finish: ok=%d '%s'\n", (int)r2.ok, r2.output.c_str());
    }
    catch (const std::exception& e) {
        std::printf("\n[error] %s\n", e.what());
        return 1;
    }
    

    std::printf("\nAI Assistant skeleton OK\n");
    return 0;
}