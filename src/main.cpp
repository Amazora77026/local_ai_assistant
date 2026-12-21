#include <cstdio>
#include <exception>
#include <fstream>
#include <string>
#include <sqlite3.h>
#include <nlohmann/json.hpp>
#include "llm/LlmEngine.h"
#include "agent/ToolRegistry.h"
#include "agent/AgentLoop.h"

int main() {
	std::printf("========================================\n");
	std::printf("  AI Assistant - skeleton check\n");
	std::printf("========================================\n");
	std::printf("[check] sqlite3: %s\n", sqlite3_libversion());
	LlmConfig lcfg;
	lcfg.model_path = "models/qwen2.5-7b-instruct-q4_k_m.gguf";
	LlmEngine engine(lcfg);
	std::printf("[check] LlmEngine: backend initialized (model=%s)\n",lcfg.model_path.c_str());
	ToolRegistry tools;
	std::printf("[check] ToolRegistry: %zu tools\n", tools.names().size());
	AgentConfig acfg;
	AgentLoop loop(engine, tools, acfg);
	loop.request_stop();
	std::printf("[check] AgentLoop: constructed, stop requested\n");
	try {
		std::ifstream f("config/config.json");
		if (f) {
			nlohmann::json j = nlohmann::json::parse(f);
			std::string model = j.value("model_path", std::string("?"));
			std::printf("[check] config.json: model=%s\n", model.c_str());
		}
		else {
			std::printf("[warn] config/config.json not found (run exe from its folder)\n");
		}
	}
	catch (const std::exception& e) {
		std::printf("[warn] config.json: %s\n", e.what());
	}
	std::printf("\nAI Assistant skeleton OK\n");
	return 0;
}