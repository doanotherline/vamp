#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace core {
    namespace logger {
#pragma region levels

        enum class level : std::uint8_t {
            debug,
            info,
            success,
            warning,
            error
        };

        void open(const char* title);
        void write(level severity, const std::string& text);

        inline void debug(const std::string& text) { write(level::debug, text); }
        inline void info(const std::string& text) { write(level::info, text); }
        inline void success(const std::string& text) { write(level::success, text); }
        inline void warning(const std::string& text) { write(level::warning, text); }
        inline void error(const std::string& text) { write(level::error, text); }

#pragma endregion
    }

#pragma region formatting

    [[nodiscard]] inline std::string hex(std::uint64_t value) {
        char text[32];
        std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(value));
        return text;
    }

#pragma endregion
}
