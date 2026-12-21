#include "llm/LlmEngine.h"
#include "llama.h"
#include <cstdio>
#include <stdexcept>

struct LlmEngine::Impl {
	LlmConfig cfg;
	//флаг инициализации бекэнда, деструктор должен знать нужен ли llama_backend_free()
	bool backend_ready = false;
};

//конструктор
LlmEngine::LlmEngine(const LlmConfig& cfg) {
	impl_ = std::make_unique<Impl>();
	impl_->cfg = cfg;
	llama_backend_init();
	impl_->backend_ready = true;
}
//деструктор
LlmEngine::~LlmEngine() {
	if (impl_ && impl_->backend_ready) {
		llama_backend_free();
	}
}

std::string LlmEngine::chat(const std::vector<Message>& messages) {
	return "[stub] LlmEngine::chat — not implemented yet";
}

std::string LlmEngine::chat_grammar(const std::vector<Message>& messages, const std::string& gbnf) {
	return "[stub] LlmEngine::chat_grammar — not implemented yet";
}