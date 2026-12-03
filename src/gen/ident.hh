#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace gen {
#pragma region reserved words

    inline constexpr std::array<std::string_view, 96> reserved_words = {
        "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break",
        "case", "catch", "char", "char16_t", "char32_t", "class", "compl", "concept", "const",
        "consteval", "constexpr", "constinit", "const_cast", "continue", "co_await", "co_return",
        "co_yield", "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum",
        "explicit", "export", "extern", "false", "float", "for", "friend", "goto", "if", "inline",
        "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq", "nullptr",
        "operator", "or", "or_eq", "private", "protected", "public", "register", "reinterpret_cast",
        "requires", "return", "short", "signed", "sizeof", "static", "static_assert", "static_cast",
        "struct", "switch", "template", "this", "thread_local", "throw", "true", "try", "typedef",
        "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile", "wchar_t",
        "while", "xor", "xor_eq", "far", "near", "interface", "min", "max"
    };

    [[nodiscard]] inline bool is_reserved(std::string_view value) {
        return std::find(reserved_words.begin(), reserved_words.end(), value) != reserved_words.end();
    }

#pragma endregion

#pragma region sanitation

    [[nodiscard]] inline bool is_identifier_body(char glyph) {
        return glyph == '_' || (glyph >= '0' && glyph <= '9') || (glyph >= 'A' && glyph <= 'Z') || (glyph >= 'a' && glyph <= 'z');
    }

    [[nodiscard]] inline std::string sanitize(std::string_view value) {
        std::string out;
        out.reserve(value.size());
        bool is_underscore_pending = false;
        for (char glyph : value) {
            if (is_identifier_body(glyph)) {
                if (is_underscore_pending && !out.empty()) out.push_back('_');
                is_underscore_pending = false;
                out.push_back(glyph);
                continue;
            }
            if (!out.empty()) is_underscore_pending = true;
        }
        if (out.empty()) return "unnamed";
        if (out.front() >= '0' && out.front() <= '9') out.insert(out.begin(), '_');
        if (is_reserved(out)) out.push_back('_');
        return out;
    }

#pragma endregion

#pragma region formatting

    [[nodiscard]] inline std::string hex_literal(std::uint64_t value) {
        char text[32];
        std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(value));
        return text;
    }

    [[nodiscard]] inline std::string escape_literal(std::string_view value) {
        std::string out;
        out.reserve(value.size() + 2);
        for (char glyph : value) {
            if (glyph == '\\' || glyph == '"') { out.push_back('\\'); out.push_back(glyph); continue; }
            if (glyph == '\n') { out += "\\n"; continue; }
            if (glyph == '\r') { out += "\\r"; continue; }
            if (glyph == '\t') { out += "\\t"; continue; }
            if (glyph < 0x20 || glyph == 0x7f) continue;
            out.push_back(glyph);
        }
        return out;
    }

#pragma endregion
}
