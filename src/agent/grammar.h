#pragma once
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace Grammar {
using nlohmann::json;
inline bool scalar(const json& value, const std::string& type) {
    return (type == "string" && value.is_string()) ||
           (type == "boolean" && value.is_boolean()) ||
           (type == "integer" && value.is_number_integer()) ||
           (type == "number" && value.is_number());
}

inline bool valid(const json& schema, const json& args) {
    if (!args.is_object()) return false;
    for (const auto& name : schema.value("required", std::vector<std::string>{}))
        if (!args.contains(name)) return false;
    const auto& props = schema.at("properties");
    for (const auto& [name, value] : args.items()) {
        if (!props.contains(name)) return false;
        const auto& prop = props.at(name);
        if (!scalar(value, prop.at("type"))) return false;
        if (prop.contains("enum")) {
            const auto& choices = prop.at("enum");
            if (std::find(choices.begin(), choices.end(), value) == choices.end()) return false;
        }
    }
    return true;
}

// Quote a literal for GBNF. JSON strings inside literals need a second quoting pass.
inline std::string literal(const std::string& s) { return json(s).dump(); }

inline std::string arguments(const json& schema) {
    if (schema.at("type") != "object" || !schema.at("properties").is_object())
        throw std::invalid_argument("Expected object schema with properties");
    const auto& props = schema.at("properties");
    auto required = schema.value("required", std::set<std::string>{});
    for (auto& key : required)
        if (!props.contains(key)) throw std::invalid_argument("Missing property: " + key);

    // Required fields first so optional fields can include their own separator.
    std::string root = "root ::= \"{\"";
    bool first = true;
    std::vector<std::string> optional;
    for (bool mandatory : {true, false}) {
        for (const auto& [name, prop] : props.items()) {
            if (required.contains(name) != mandatory) continue;
            auto type = prop.at("type").get<std::string>();
            if (type != "string" && type != "integer" && type != "boolean" && type != "number")
                throw std::invalid_argument("Unsupported argument type: " + type);
            for (const auto& [field, _] : prop.items())
                if (field != "type" && field != "enum" && field != "description")
                    throw std::invalid_argument("Unsupported constraint: " + field);
            std::string rule = type;
            if (prop.contains("enum")) {
                const auto& values = prop.at("enum");
                if (!values.is_array() || values.empty()) throw std::invalid_argument("Empty enum");
                rule = "(";
                for (auto& value : values) {
                    if (!scalar(value, type)) throw std::invalid_argument("Wrong enum type");
                    if (rule.size() > 1) rule += " | ";
                    rule += literal(value.dump());
                }
                rule += ")";
            }
            auto pair = literal(json(name).dump() + ":") + " " + rule;
            if (mandatory) {
                root += (first ? " " : " \",\" ") + pair;
                first = false;
            } else if (!first) {
                root += " (\",\" " + pair + ")?";
            } else {
                optional.push_back(pair);
            }
        }
    }
    if (!optional.empty()) {
        root += " (";
        for (size_t i = 0; i < optional.size(); ++i) {
            if (i) root += " | ";
            root += optional[i];
            for (size_t j = i+1; j < optional.size(); ++j)
                root += " (\",\" " + optional[j] + ")?";
        }
        root += ")?";
    }
    return root + R"GBNF( "}"
string ::= "\"" ([^"\\\x00-\x1F] | "\\" (["\\/bfnrt] | "u" [0-9a-fA-F]{4}))* "\""
integer ::= "-"? ("0" | [1-9] [0-9]*)
number ::= integer ("." [0-9]+)? ([eE] [+-]? [0-9]+)?
boolean ::= "true" | "false"
)GBNF";
}
}
