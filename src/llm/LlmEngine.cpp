#include <algorithm>
#include "llm/LlmEngine.h"
#include "llama.h"
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <cstring>

struct LlmEngine::Impl {
	LlmConfig cfg;
	llama_model* model = nullptr;
	llama_context* ctx = nullptr;
	const llama_vocab* vocab = nullptr;
	bool model_ready = false;
};

//конструктор
LlmEngine::LlmEngine(const LlmConfig& cfg) {
	impl_ = std::make_unique<Impl>();
	impl_->cfg = cfg;
	llama_log_set([](ggml_log_level level, const char* text, void* /*user_data*/) {
		if (level == GGML_LOG_LEVEL_ERROR) {
			std::fprintf(stderr, "%s", text);
		}
		}, nullptr);
	ggml_log_set([](ggml_log_level level, const char* text, void* /*user_data*/) {
		if (level == GGML_LOG_LEVEL_ERROR) {
			std::fprintf(stderr, "%s", text);
		}
		}, nullptr);
    // Both engines share llama.cpp's process-wide backend.
    struct Backend {
        Backend() { llama_backend_init(); }
        ~Backend() { llama_backend_free(); }
    };
    static Backend backend;
	FILE* model = std::fopen(cfg.model_path.c_str(), "rb");
	if (model == nullptr) {
		throw std::runtime_error("model file not found: " + cfg.model_path);
	}
	else
	{
		std::fclose(model);
	}
	llama_model_params mparams = llama_model_default_params();
	mparams.n_gpu_layers = cfg.n_gpu_layers;
    ggml_backend_dev_t no_devices[] = {nullptr};
    if (cfg.n_gpu_layers == 0) mparams.devices = no_devices;
	impl_->model = llama_model_load_from_file(cfg.model_path.c_str(), mparams);
	if (impl_->model == nullptr) {
		throw std::runtime_error("failed to load model: " + cfg.model_path);
	}
	llama_context_params cparams = llama_context_default_params();
	cparams.n_ctx = cfg.n_ctx;
    if (cfg.n_gpu_layers == 0) {
        cparams.offload_kqv = false;
        cparams.op_offload = false;
    }
	cparams.n_batch = cfg.n_batch;
	if (cfg.n_threads > 0) {
		cparams.n_threads = cfg.n_threads;
        cparams.n_threads_batch = cfg.n_threads;
	}
	impl_->ctx = llama_init_from_model(impl_->model, cparams);
	if (impl_->ctx == nullptr) {
		llama_model_free(impl_->model);
		impl_->model = nullptr;
		throw std::runtime_error("failed to create context");
	}
	impl_->vocab = llama_model_get_vocab(impl_->model);
	impl_->model_ready = true;
}
//деструктор
LlmEngine::~LlmEngine() {
	if (impl_ && impl_->model_ready) {
		if (impl_->ctx) {
			llama_free(impl_->ctx);
		}
		if (impl_->model) {
			llama_model_free(impl_->model);
		}
	}

}

std::string LlmEngine::chat(const std::vector<Message>& messages) {
	std::vector<llama_chat_message> chat_msgs;
	chat_msgs.reserve(messages.size());
	for (const Message& i : messages) {
		chat_msgs.push_back({ i.role.c_str(), i.content.c_str() });
	}
	const char* tmpl = llama_model_chat_template(impl_->model, nullptr);
	std::vector<char> buf(4096);
	int32_t n = llama_chat_apply_template(tmpl, chat_msgs.data(), chat_msgs.size(), true, buf.data(), (int32_t)buf.size());
	if (n < 0) {
		throw std::runtime_error("chat template apply failed");
	}
	else if (n > (int32_t)buf.size()) {
		buf.resize(n);
		n = llama_chat_apply_template(tmpl, chat_msgs.data(), chat_msgs.size(), true, buf.data(), (int32_t)buf.size());
	}
	std::string prompt(buf.data(), n);
	std::vector<llama_token> tokens(prompt.size() + 256);
	int32_t n_tok = llama_tokenize(impl_->vocab, prompt.c_str(), (int32_t)prompt.size(), tokens.data(), (int32_t)tokens.size(), /*add_special=*/true, /*parse_special=*/true);
	if (n_tok < 0) {
		tokens.resize(-n_tok);
		n_tok = llama_tokenize(impl_->vocab, prompt.c_str(), (int32_t)prompt.size(), tokens.data(), (int32_t)tokens.size(), /*add_special=*/true, /*parse_special=*/true);
		if (n_tok < 0) {
			throw std::runtime_error("tokenize failed");
		}
	}
	tokens.resize(n_tok);
	// The caller supplies the entire history on every step.
    auto* ctx = impl_->ctx;
    llama_memory_clear(llama_get_memory(ctx), true);
    if (tokens.size() + impl_->cfg.max_tokens > llama_n_ctx(ctx))
        throw std::runtime_error("Prompt exceeds context budget");
    for (size_t pos = 0; pos < tokens.size();) {
        auto count = std::min<size_t>(llama_n_batch(ctx), tokens.size() - pos);
        auto batch = llama_batch_get_one(tokens.data() + pos, static_cast<int32_t>(count));
        if (llama_decode(ctx, batch) != 0)
            throw std::runtime_error("llama_decode(prompt) failed");
        pos += count;
    }
	llama_sampler* smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
	llama_sampler_chain_add(smpl, llama_sampler_init_top_k(40));
	llama_sampler_chain_add(smpl, llama_sampler_init_top_p(0.9f, 1));
	llama_sampler_chain_add(smpl, llama_sampler_init_temp(impl_->cfg.temperature));
	llama_sampler_chain_add(smpl, llama_sampler_init_dist(impl_->cfg.seed >= 0 ? impl_->cfg.seed : LLAMA_DEFAULT_SEED));
	std::string result;
	result.reserve(256);
	for (int i = 0; i < impl_->cfg.max_tokens; ++i) {
		llama_token id = llama_sampler_sample(smpl, impl_->ctx, -1);
		if (llama_vocab_is_eog(impl_->vocab, id)) {
			break;
		}
		char piece[256];
		int32_t n_piece = llama_token_to_piece(impl_->vocab, id, piece, sizeof(piece), 0, true);
		if (n_piece < 0) {
			std::vector<char> big(-n_piece);
			n_piece = llama_token_to_piece(impl_->vocab, id, big.data(), (int32_t)big.size(), 0, true);
			if (n_piece > 0) {
				result.append(big.data(), n_piece);
			}
		}
		else if (n_piece > 0) {
			result.append(piece, n_piece);
		}
		llama_batch nb = llama_batch_get_one(&id, 1);
		if (llama_decode(impl_->ctx, nb) != 0) {
			llama_sampler_free(smpl);
			throw std::runtime_error("llama_decode(step) failed");
		}
	}
	llama_sampler_free(smpl);
	return result;
}

std::string LlmEngine::chat_grammar(const std::vector<Message>& messages,
	const std::string& gbnf) {
	if (gbnf.empty()) {
		return chat(messages);
	}

	// --- 1. chat-шаблон ---
	std::vector<llama_chat_message> chat_msgs;
	chat_msgs.reserve(messages.size());
	for (const Message& m : messages) {
		chat_msgs.push_back({ m.role.c_str(), m.content.c_str() });
	}

	const char* tmpl = llama_model_chat_template(impl_->model, nullptr);
	std::vector<char> buf(4096);
	int32_t n = llama_chat_apply_template(tmpl, chat_msgs.data(), chat_msgs.size(),
		true, buf.data(), (int32_t)buf.size());
	if (n < 0) {
		throw std::runtime_error("chat template apply failed");
	}
	else if (n > (int32_t)buf.size()) {
		buf.resize(n);
		n = llama_chat_apply_template(tmpl, chat_msgs.data(), chat_msgs.size(),
			true, buf.data(), (int32_t)buf.size());
		if (n < 0) {
			throw std::runtime_error("chat template apply failed (retry)");
		}
	}
	std::string prompt(buf.data(), n);

	// --- 2. токенизация ---
	std::vector<llama_token> tokens(prompt.size() + 256);
	int32_t n_tok = llama_tokenize(impl_->vocab, prompt.c_str(), (int32_t)prompt.size(),
		tokens.data(), (int32_t)tokens.size(),
		/*add_special=*/true, /*parse_special=*/true);
	if (n_tok < 0) {
		tokens.resize(-n_tok);
		n_tok = llama_tokenize(impl_->vocab, prompt.c_str(), (int32_t)prompt.size(),
			tokens.data(), (int32_t)tokens.size(),
			/*add_special=*/true, /*parse_special=*/true);
		if (n_tok < 0) {
			throw std::runtime_error("tokenize failed");
		}
	}
	tokens.resize(n_tok);

	// --- 3. decode промпта ---
	// The caller supplies the entire history on every step.
    auto* ctx = impl_->ctx;
    llama_memory_clear(llama_get_memory(ctx), true);
    if (tokens.size() + impl_->cfg.max_tokens > llama_n_ctx(ctx))
        throw std::runtime_error("Prompt exceeds context budget");
    for (size_t pos = 0; pos < tokens.size();) {
        auto count = std::min<size_t>(llama_n_batch(ctx), tokens.size() - pos);
        auto batch = llama_batch_get_one(tokens.data() + pos, static_cast<int32_t>(count));
        if (llama_decode(ctx, batch) != 0)
            throw std::runtime_error("llama_decode(prompt) failed");
        pos += count;
    }

	// --- 4. цепочка сэмплеров: top_k -> top_p -> temp -> GRAMMAR -> dist ---
	llama_sampler* smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
	llama_sampler* grammar = llama_sampler_init_grammar(impl_->vocab, gbnf.c_str(), "root");
	if (!grammar) {
		llama_sampler_free(smpl);
		throw std::runtime_error("failed to init GBNF grammar (check grammar.h)");
	}
	llama_sampler_chain_add(smpl, grammar);

	llama_sampler_chain_add(smpl, llama_sampler_init_greedy());

	// --- 5. цикл генерации (как в chat) ---
	std::string result;
	result.reserve(256);
	for (int i = 0; i < impl_->cfg.max_tokens; ++i) {
		llama_token id = llama_sampler_sample(smpl, impl_->ctx, -1);
		if (llama_vocab_is_eog(impl_->vocab, id)) {
			break;
		}

		char piece[256];
		int32_t n_piece = llama_token_to_piece(impl_->vocab, id, piece, sizeof(piece), 0, true);
		if (n_piece < 0) {
			std::vector<char> big(-n_piece);
			n_piece = llama_token_to_piece(impl_->vocab, id, big.data(), (int32_t)big.size(), 0, true);
			if (n_piece > 0) result.append(big.data(), n_piece);
		}
		else if (n_piece > 0) {
			result.append(piece, n_piece);
		}

		llama_batch nb = llama_batch_get_one(&id, 1);
		if (llama_decode(impl_->ctx, nb) != 0) {
			llama_sampler_free(smpl);
			throw std::runtime_error("llama_decode(step) failed");
		}
	}

	llama_sampler_free(smpl);
	return result;
}
