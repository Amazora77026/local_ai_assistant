#pragma once
#include <windows.h>
#include <iostream>
#include <functional>

inline thread_local std::function<bool(std::string&)> interactiveInput;
#include <string>

// ReadConsoleA under CP_UTF8 can replace non-ASCII input with NUL on Windows 10.
inline bool readLineUtf8(std::string& line) {
    if (interactiveInput) return interactiveInput(line);
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(input, &mode)) {
        std::wstring wide;
        do {
            wchar_t buffer[512];
            DWORD count = 0;
            if (!ReadConsoleW(input, buffer, 512, &count, nullptr) || !count) return false;
            wide.append(buffer, count);
        } while (wide.back() != L'\n');
        wide.pop_back();
        if (!wide.empty() && wide.back() == L'\r') wide.pop_back();
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
            int(wide.size()), nullptr, 0, nullptr, nullptr);
        if (!size && !wide.empty()) return false;
        line.resize(size);
        if (size) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(),
            int(wide.size()), line.data(), size, nullptr, nullptr);
    } else if (!std::getline(std::cin, line)) {
        return false;
    }
    if (line.find('\0') != std::string::npos ||
        (!line.empty() && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
            line.data(), int(line.size()), nullptr, 0))) {
        std::cerr << "Ошибка ввода: ожидается UTF-8 без нулевых байтов.\n";
        line.clear();
    }
    return true;
}
