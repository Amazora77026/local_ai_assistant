#pragma once
#include <memory>
#include <string>
#include <vector>

struct Message
{
	//роли system user assistant tool
	std::string role;
	//текст сообщения
	std::string content;
};

struct LlmConfig {
	//без дефолтного значения - выбирается юзером
	std::string model_path;
	//размер контекста
	int n_ctx = 8192;
	//слои gpu - 99 все
	int n_gpu_layers = 99;
	//потоки cpu
	int n_threads = 0;
	//размер батча
	int n_batch = 512;
	//темпиратура сэмплинга
	float temperature = 0.2f;
	//максимум токенов в ответе
	int max_tokens = 512;
	//сид генератора -1 случайный
	int seed = -1;
};

class LlmEngine {
public:
	explicit LlmEngine(const LlmConfig& cfg);
	~LlmEngine();
	//копирование удалено перемещение по умолчанию
	LlmEngine(const LlmEngine&) = delete;
	LlmEngine& operator=(const LlmEngine&) = delete;
	LlmEngine(LlmEngine&&) = default;
	LlmEngine& operator=(LlmEngine&&) = default;
	//метод сгенерить ответ
	std::string chat(const std::vector<Message>& messages);
	//метод с gbnf-грамматикой
	std::string chat_grammar(const std::vector<Message>& messages, const std::string& gbnf);
private:
	//forward declaration будет в .cpp
	struct Impl;
	std::unique_ptr<Impl> impl_;
};