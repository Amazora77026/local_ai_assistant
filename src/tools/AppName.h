#pragma once
#include <string>
#include <string_view>

namespace AppName {
inline bool hasRussian(std::wstring_view value) {
    for (auto c : value)
        if ((c >= L'а' && c <= L'я') || c == L'ё') return true;
    return false;
}

// Inputs are already lowercase. Build comparable keys, never executable paths.
inline std::wstring sound(std::wstring_view value) {
    static constexpr std::wstring_view letters[] = {
        L"a",L"b",L"v",L"g",L"d",L"e",L"zh",L"z",L"i",L"y",L"k",L"l",L"m",L"n",L"o",L"p",
        L"r",L"s",L"t",L"u",L"f",L"h",L"ts",L"ch",L"sh",L"sch",L"",L"i",L"",L"e",L"yu",L"ya"
    };
    struct Rule { std::wstring_view spelling, sound; };
    static constexpr Rule rules[] = {
        {L"chr", L"hr"}, {L"ch", L"ch"}, {L"ck", L"k"}, {L"ph", L"f"},
        {L"oo", L"u"}, {L"ea", L"i"}, {L"ee", L"i"}, {L"ai", L"ey"},
        {L"sh", L"sh"}, {L"tion", L"shn"}, {L"tch", L"ch"}
    };
    std::wstring out;
    while (!value.empty()) {
        bool matched = false;
        for (auto rule : rules) {
            if (!value.starts_with(rule.spelling)) continue;
            out += rule.sound;
            value.remove_prefix(rule.spelling.size());
            matched = true;
            break;
        }
        if (matched) continue;
        wchar_t c = value.front();
        value.remove_prefix(1);
        if (c >= L'а' && c <= L'я') out += letters[c-L'а'];
        else if (c == L'ё') out += L"yo";
        else if (c == L'c') out += !value.empty() && std::wstring_view(L"eiy").find(value.front()) != std::wstring_view::npos ? L's' : L'k';
        else if (c == L'x') out += L"ks";
        else if (c == L'w') out += L'v';
        else if (c == L'e' && (value.empty() || value.front() == L' ') && out.size() >= 3) continue;
        else if (c != L' ' && c != L'-' && c != L'_' && c != L'.') out += c;
    }
    return out;
}

// A single spelling error can suggest an app, but cannot authorize a launch.
inline bool oneEditAway(std::wstring_view a, std::wstring_view b) {
    if (a.size() < 5 || b.size() < 5) return false;
    if (a.size() > b.size()) return oneEditAway(b, a);
    if (b.size() - a.size() > 1) return false;
    size_t i = 0;
    while (i < a.size() && a[i] == b[i]) ++i;
    if (i == a.size()) return true;
    return a.substr(i + (a.size() == b.size())) == b.substr(i + 1);
}
}
