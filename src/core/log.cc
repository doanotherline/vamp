#include "log.hh"
#include <windows.h>

namespace core {
    namespace logger {
        namespace detail {
            struct channel {
                FILE* stream = nullptr;
                CRITICAL_SECTION guard{};
                bool is_guarded = false;
            };

            channel& state() {
                static channel value;
                return value;
            }

            WORD colour_of(level severity) {
                if (severity == level::debug) return FOREGROUND_BLUE | FOREGROUND_GREEN;
                if (severity == level::success) return FOREGROUND_GREEN | FOREGROUND_INTENSITY;
                if (severity == level::warning) return FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
                if (severity == level::error) return FOREGROUND_RED | FOREGROUND_INTENSITY;
                return FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
            }
        }

#pragma region console

        void open(const char* title) {
            detail::channel& current = detail::state();
            if (!current.is_guarded) { InitializeCriticalSection(&current.guard); current.is_guarded = true; }
            if (current.stream) return;
            if (!AllocConsole() && !GetConsoleWindow()) return;

            freopen_s(&current.stream, "CONOUT$", "w", stdout);
            if (title) SetConsoleTitleA(title);
        }

        void write(level severity, const std::string& text) {
            detail::channel& current = detail::state();
            if (!current.stream) return;

            EnterCriticalSection(&current.guard);
            HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
            CONSOLE_SCREEN_BUFFER_INFO previous{};
            const bool is_restorable = GetConsoleScreenBufferInfo(console, &previous) != FALSE;
            SetConsoleTextAttribute(console, detail::colour_of(severity));
            std::fputs(text.c_str(), current.stream);
            std::fputc('\n', current.stream);
            std::fflush(current.stream);
            if (is_restorable) SetConsoleTextAttribute(console, previous.wAttributes);
            LeaveCriticalSection(&current.guard);
        }

#pragma endregion
    }
}
