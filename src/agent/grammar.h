#pragma once

// GBNF-грамматика для tool-call JSON.
// Формат: {"tool": "имя", "args": {...}}
//   - "tool" — строка, ASCII-идентификатор инструмента (open_app, type_text, finish...)
//   - "args" — объект с произвольными парами ключ: значение (может быть пустым {})
//   - значения: string | number | true | false | null
//
// Строки допускают UTF-8 (для русского текста в type_text), но не содержат " и \.
// Пробелы (\t, \n, пробел) разрешены везде между токенами.
//
// Правила llama.cpp GBNF:
//   a ::= b        — определение
//   "abc"          — литерал
//   [a-z]          — символ из диапазона; [^...] — любой КРОМЕ
//   a | b          — альтернатива; a* / a+ / a? — повторения
//   \t \n \" \\    — escape-последовательности внутри строк и классов
constexpr const char* TOOL_CALL_GRAMMAR = R"GBNF(
root   ::= "{" ws "\"tool\"" ws ":" ws string ws "," ws "\"args\"" ws ":" ws args ws "}"

ws     ::= [ \t\n]*

string ::= "\"" [^"\\]* "\""

number ::= "-"? [0-9]+ ("." [0-9]+)? ([eE] [+-]? [0-9]+)?

args   ::= "{" ws (pair (ws "," ws pair)*)? ws "}"

pair   ::= string ws ":" ws value

value  ::= string | number | "true" | "false" | "null"
)GBNF";