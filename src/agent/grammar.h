#pragma once

// Каждый инструмент принимает ровно один строковый аргумент.
constexpr const char* TOOL_CALL_GRAMMAR = R"GBNF(
root ::= "{\"tool\":\"" (open | type | finish) "}}"
open ::= "open_app\",\"args\":{\"name\":\"" ("notepad" | "calc" | "mspaint" | "explorer") "\""
type ::= "type_text\",\"args\":{\"text\":" string
finish ::= "finish\",\"args\":{\"text\":" string
string ::= "\"" ([^"\\\x00-\x1F] | "\\" (["\\/bfnrt] | "u" [0-9a-fA-F]{4}))+ "\""
)GBNF";
