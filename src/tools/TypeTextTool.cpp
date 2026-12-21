#include "tools/TypeTextTool.h"
#include <windows.h>
#include <vector>

std::string TypeTextTool::name() const {
	return "type_text";
}

std::string TypeTextTool::description() const {
	return "Type text into the active window. args: {\"text\": \"hello\"}";
}

std::string TypeTextTool::args_schema() const {
	return R"({"type":"object","properties":{"text":{"type":"string"}},"required":["text"]})";
}

ToolResult TypeTextTool::invoke(const nlohmann::json& args) {
	if (!args.contains("text") || !args["text"].is_string()) {
		return { false, "нету аргумента 'text' или он неверный" };
	}
	std::string text = args["text"].get<std::string>();
	if (text.empty()) {
		return { true, "empty text, nothing to type" };
	}
	int wlen = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0);
	std::wstring wtext(wlen, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), &wtext[0], wlen);
	std::vector<INPUT> inputs;
	inputs.reserve(wtext.size() * 2);
	for (wchar_t ch : wtext) {
		INPUT down{};
		down.type = INPUT_KEYBOARD;
		down.ki.wVk = 0;
		down.ki.wScan = ch;
		down.ki.dwFlags = KEYEVENTF_UNICODE;
		inputs.push_back(down);

		INPUT up{};
		up.type = INPUT_KEYBOARD;
		up.ki.wVk = 0;
		up.ki.wScan = ch;
		up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
		inputs.push_back(up);
	}
	UINT sent = SendInput((UINT)inputs.size(), inputs.data(), sizeof(INPUT));
	if (sent != (UINT)inputs.size()) {
		return { false, "SendInput: " + std::to_string(sent) + " of " + std::to_string(inputs.size()) };
	}
	return { true, "typed " + std::to_string(wtext.size()) + " chars" };
}